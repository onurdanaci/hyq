# map/effects — first-order change-impact index

Open the cards listed below **before** editing any file on the left.

| If you are touching... | Open these cards first | Must NOT impact (enforced by `check_boundaries.py`) |
|---|---|---|
| `include/hyq/core.h` or `py/` `ctypes` structs | [hyq-core-vtables](../objects/abi/hyq-core-vtables.md), [hyq-run-loop](../processes/hyq-run-loop.md) | Requires approved proposal after Phase 0 freeze |
| `include/hyq/device.h`, `compile/`, `sim/`, or `hardware_configs/` | [hyq-hardware](../objects/device/hyq-hardware.md) | `core/`, `opt/`, `alg/` |
| `core/src/hyq_run.c` or `core/src/wrappers.c` | [hyq-run-loop](../processes/hyq-run-loop.md) | `compile/`, `opt/` |

## External Consumers Pointing Into This Repo
- **Antigravity VS Code** reads `AGENTS.md`, `.agents/skills/icm-architect/`, and `agent_notebook/rounds/`.
- **Claude Code VS Code** reads `CLAUDE.md` (`@AGENTS.md`), `.claude/skills/icm-architect/`, and `agent_notebook/rounds/`.
- **Tailscale Laptops & ALICE/DelftBlue Slurm scripts** invoke `Makefile` / `CMakeLists.txt` and write records back via `_tools/dispatch.py`.
