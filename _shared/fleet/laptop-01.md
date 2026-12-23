---
title: laptop-01 (Tailscale Sanitizer & Fast CI Node)
type: fleet-target
status: configure-via-questionnaire
---

# laptop-01 — Tailscale sanitizer and fast build node

- **Transport:** Tailscale SSH (`HYQ_HOST_LAPTOP_01`, default SSH alias `laptop-01`)
- **Workspace Path:** `~/hyq_work/qiskit_scaluq_c`
- **Python Venv:** `~/venvs/hyq-dev/bin/python`
- **Toolchain:** Clang / GCC with `-fsanitize=address,undefined -fno-omit-frame-pointer`
- **Assigned Workloads:** Phase 0–3 fast compiles, C99 pedantic checks, ASan/UBSan test suites up to 10 qubits.
