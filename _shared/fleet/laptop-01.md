---
title: laptop-01 (Tailscale Sanitizer & Fast CI Node)
type: fleet-target
status: active
---

# laptop-01 — Tailscale sanitizer and fast build node

- **Confirmed Machine:** Linux GPU laptop, Ubuntu 22.04, GCC 11.4 (owner-approved at `r001/04_aufhebung`, 2026-12-23)
- **Transport:** Tailscale SSH (`HYQ_HOST_LAPTOP_01`, verified `odanaci@odanaci-creator-m16-a11ud`, default SSH alias `laptop-01`)
- **Workspace Path:** `~/hyq_work/qiskit_scaluq_c`
- **Python Venv:** `~/venvs/hyq-dev/bin/python`
- **Toolchain:** GCC 11.4 / Clang with working `-fsanitize=address,undefined -fno-omit-frame-pointer` (`r001`: `make test-asan` pass, `run_polemos.sh` 33/33 hold)
- **Assigned Workloads:** Phase 0–3 fast compiles, C99 pedantic checks, ASan/UBSan test suites up to 10 qubits.
