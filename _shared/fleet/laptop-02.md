---
title: laptop-02 (Tailscale Compiler & IBM Calibration Node)
type: fleet-target
status: configure-via-questionnaire
---

# laptop-02 — Tailscale compiler and daily IBM calibration node

- **Transport:** Tailscale SSH (`HYQ_HOST_LAPTOP_02`, default SSH alias `laptop-02`)
- **Workspace Path:** `~/hyq_work/qiskit_scaluq_c`
- **Python Venv:** `~/venvs/hyq-compile/bin/python` (`qiskit==2.6.3`, `qiskit-ibm-runtime`, `pytket==2.18.6`)
- **Toolchain:** C/C++17 + Qiskit C shared library + TKET C++ headers/libs
- **Assigned Workloads:** `compile/` pure-C linkage tests, symbolic rebinding accuracy checks, daily `python3 _tools/fetch_ibm_cal.py --device ibm_torino`.
- **Credential Rule:** Reads `IBM_QUANTUM_TOKEN` from remote shell environment only; never writes tokens to disk.
