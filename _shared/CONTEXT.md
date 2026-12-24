# _shared — L3 factory reference router

Stable rules, mathematical specifications, trap ledgers, and compute-fleet cards. Load ONLY the specific slice named in your task's `## Inputs`; never load this entire directory at once.

| Slice | Token Budget | Who loads it |
|---|---|---|
| [abi-rules.md](abi-rules.md) | ~650 tok | Any C/C++ or `ctypes` strike/audit touching headers, memory, RNG, or status codes |
| [noise-math.md](noise-math.md) | ~1,050 tok | `sim`, `compile`, and calibration CP-positivity verification tasks |
| [honesty-rules.md](honesty-rules.md) | ~500 tok | `alg`, `acceptance`, and `03_polemos` red-team auditors |
| [polemos-protocol.md](polemos-protocol.md) | ~750 tok | Orchestrator (Neon), Carbon, Helium, and Claude Opus Hitman round participants |
| [traps.md](traps.md) | ~700 tok | Builders before `02_strike` and auditors during `03_polemos` / `04_aufhebung` |
| [git-sync.md](git-sync.md) | ~500 tok | All agents (Neon, Carbon, Helium, Claude Opus) before/after every round stage |
| [fleet/CONTEXT.md](fleet/CONTEXT.md) | ~450 tok | Agents dispatching builds/tests to Tailscale laptops, ALICE, or DelftBlue |
| [blueprint.md](blueprint.md) | ~5,500 tok | **Umbrella Charter:** Orchestrator (Neon), Carbon during disputes, and human owner ONLY |
| [roadmap-v2.md](roadmap-v2.md) | ~1,300 tok | **Phases 6–8 Roadmap:** Orchestrator (Neon), Carbon during design, and human owner ONLY |
