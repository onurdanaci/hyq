---
title: laptop-02 (Tailscale Compiler & IBM Calibration Node)
type: fleet-target
status: active
---

# laptop-02 — Tailscale compiler and daily IBM calibration node

- **Confirmed Machine:** MacBook Pro, Apple clang 21 (owner-approved at `r001/04_aufhebung`, 2026-12-23)
- **Transport:** Tailscale SSH (`HYQ_HOST_LAPTOP_02`, verified `danac001@surf-macbookpro`, default SSH alias `laptop-02`)
- **Workspace Path:** `~/hyq_work/qiskit_scaluq_c`
- **Qiskit C `2.6.3`:** Built from source user-local at `QISKIT_C_ROOT=$HOME/hyq_work/deps/qiskit-2.6.3/dist/c` (`libqiskit`, zero `libpython` linkage; `~/venvs/hyq-compile` does not exist on this host)
- **Toolchain:** Apple clang 21 & Homebrew clang 23 (both with working `-fsanitize=address,undefined`; `r001` 33/33 hold, `r002` Qiskit C spike pass)
- **Assigned Workloads:** `compile/` pure-C linkage tests, symbolic rebinding accuracy checks, daily `python3 _tools/fetch_ibm_cal.py --device ibm_torino`.
- **Credential Rule:** Reads `IBM_QUANTUM_TOKEN` from remote shell environment only; never writes tokens to disk.
